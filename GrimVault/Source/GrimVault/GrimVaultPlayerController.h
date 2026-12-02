// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SGrimVaultCharacterWindow.h"
#include "GrimVaultPlayerController.generated.h"

class UGrimVaultConsole;
class UInputAction;
class UInputMappingContext;
class SGrimVaultPauseMenu;
struct FInputActionValue;

/**
 * Action-RPG controls with a visible cursor (the hero faces it): WASD movement lives on AGrimVaultCharacter;
 * Left Mouse Button triggers the primary Sword Attack slot with soft auto-aim towards the cursor;
 * Right Mouse Button performs a Roll Dodge in the WASD input direction (or facing direction);
 * Key 1 triggers Elemental Strike (lightning wave, falls back to Sword Attack when out of mana).
 * Xbox gamepad: left stick moves, right stick aims, X attack, B dodge, RT Elemental Strike.
 */
UCLASS()
class GRIMVAULT_API AGrimVaultPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGrimVaultPlayerController();

	/** True once a gamepad was the last device used (until the mouse moves or clicks): the hero aims with the sticks and the cursor hides. */
	bool IsUsingGamepad() const { return bUsingGamepad; }

	/** Opens the character window on the given tab, or closes it when that tab is already shown. */
	void ToggleCharacterWindow(EGrimVaultCharacterTab Tab);
	void CloseCharacterWindow();
	/** Gives the open window the UI input back (after the console closed on top of it). */
	void FocusCharacterWindow();
	bool IsCharacterWindowOpen() const { return CharacterWindow.IsValid(); }

	/** Pauses the game under the pause menu (Esc, gamepad Start). */
	void OpenPauseMenu();
	void ClosePauseMenu();
	bool IsPauseMenuOpen() const { return PauseMenu.IsValid(); }
	/** The character window on top of the pause menu; the game stays paused and closing it returns to the menu. */
	void OpenCharacterFromPause();
	void OpenConsole();
	bool IsConsoleOpen() const;
	/** Hands input to the topmost open layer: character window, pause menu or the game. */
	void RestoreInputFocus();
	/** A widget that owns the input saw this kind of device in use. */
	void NotifyInputDevice(bool bGamepad) { SetUsingGamepad(bGamepad); }

	/** Debug console helpers to test HUD orb fill levels. */
	UFUNCTION(Exec)
	void HeroSetHealth(float Value);

	UFUNCTION(Exec)
	void HeroSetMana(float Value);

	UFUNCTION(Exec)
	void HeroSetDamage(float Value);

	UFUNCTION(Exec)
	void HeroSetMoveSpeedBonus(float PercentBonus);

	/** HeroSetStat STR|DEX|MAG|VIT <value>: sets the base attribute (debug). */
	UFUNCTION(Exec)
	void HeroSetStat(const FString& Name, float Value);

	UFUNCTION(Exec)
	void HeroSetLevel(int32 Level);

	/** Logs every derived stat and prints it on screen. */
	UFUNCTION(Exec)
	void HeroPrintStats();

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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

private:
	void SetUsingGamepad(bool bUsing);

	bool bUsingGamepad = false;

	/** Developer console toggled with the tilde key. */
	UPROPERTY(Transient)
	TObjectPtr<UGrimVaultConsole> Console;

	/** Character sheet / equipment window (C, I, or from the pause menu); null while closed. */
	TSharedPtr<SGrimVaultCharacterWindow> CharacterWindow;

	/** Null while the game is not paused by the menu. */
	TSharedPtr<SGrimVaultPauseMenu> PauseMenu;

#if !UE_BUILD_SHIPPING
	/** -PauseMenuShot=Root,Key=Gamepad_Special_Right,...: opens pages (with a screenshot) or presses keys, logs the state and quits (testing). */
	void StartPauseMenuShots();
	bool TickPauseMenuShots(float DeltaSeconds);
	TArray<FString> ShotSteps;
	int32 ShotPhase = 0;
	double ShotNextTime = 0.0;
	FTSTicker::FDelegateHandle ShotTicker;
#endif

	/** Left button / primary slot: the hero attacks towards the cursor with soft auto-aim. */
	void OnPrimaryAttack();
	/** Skill slot 1 (1 / RT): lightning wave sword extension, or regular attack when out of mana. */
	void OnElementalStrike();
	/** Right button: the hero performs a roll dodge in the WASD direction (or facing direction). */
	void OnDodge();

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PrimaryAttackAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ElementalStrikeAction;
};
