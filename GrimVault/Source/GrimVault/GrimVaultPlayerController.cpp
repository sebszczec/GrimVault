// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPlayerController.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultConsole.h"
#include "GrimVaultEnemyAIComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"

namespace
{
	// Analog value above which a gamepad key counts as deliberate input rather than drift.
	constexpr float GamepadActivityThreshold = 0.35f;

	// Below the developer console (1000), above the HUD.
	constexpr int32 CharacterWindowZOrder = 900;
}

AGrimVaultPlayerController::AGrimVaultPlayerController()
{
	bShowMouseCursor = true;
}

void AGrimVaultPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);

	Console = NewObject<UGrimVaultConsole>(this);
	Console->Init(this);
}

void AGrimVaultPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseCharacterWindow();
	Super::EndPlay(EndPlayReason);
}

void AGrimVaultPlayerController::ToggleCharacterWindow(EGrimVaultCharacterTab Tab)
{
	if (CharacterWindow.IsValid())
	{
		if (CharacterWindow->GetTab() == Tab)
		{
			CloseCharacterWindow();
		}
		else
		{
			CharacterWindow->SetTab(Tab);
		}
		return;
	}

	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn());
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Hero || !Viewport)
	{
		return;
	}

	CharacterWindow = SNew(SGrimVaultCharacterWindow)
		.Hero(Hero)
		.Tab(Tab)
		.OnClose(FSimpleDelegate::CreateUObject(this, &AGrimVaultPlayerController::CloseCharacterWindow))
		.OnOpenConsole(FSimpleDelegate::CreateLambda([this]()
		{
			// The console draws above the window (higher z-order) and takes the input until it closes.
			if (Console)
			{
				Console->Open();
			}
		}));
	Viewport->AddViewportWidgetContent(CharacterWindow.ToSharedRef(), CharacterWindowZOrder);

	// Stop the hero: keys held while the window opens would never see their release.
	FlushPressedKeys();
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(CharacterWindow);
	SetInputMode(InputMode);
	// Moves keyboard / gamepad focus onto the first button of the tab.
	CharacterWindow->SetTab(Tab);
}

void AGrimVaultPlayerController::FocusCharacterWindow()
{
	if (!CharacterWindow.IsValid())
	{
		return;
	}
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(CharacterWindow);
	SetInputMode(InputMode);
	CharacterWindow->SetTab(CharacterWindow->GetTab());
}

void AGrimVaultPlayerController::CloseCharacterWindow()
{
	if (!CharacterWindow.IsValid())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(CharacterWindow.ToSharedRef());
		}
	}
	CharacterWindow.Reset();

	// Same input mode as BeginPlay.
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
}

void AGrimVaultPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	PrimaryAttackAction = NewObject<UInputAction>(this);
	PrimaryAttackAction->ValueType = EInputActionValueType::Boolean;

	ElementalStrikeAction = NewObject<UInputAction>(this);
	ElementalStrikeAction->ValueType = EInputActionValueType::Boolean;

	InputContext = NewObject<UInputMappingContext>(this);
	InputContext->MapKey(PrimaryAttackAction, EKeys::LeftMouseButton);
	InputContext->MapKey(PrimaryAttackAction, EKeys::Gamepad_FaceButton_Left);
	InputContext->MapKey(ElementalStrikeAction, EKeys::One);
	InputContext->MapKey(ElementalStrikeAction, EKeys::Gamepad_RightTrigger);

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(InputContext, 1);
	}

	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(InputComponent);
	// Triggered fires every frame while held, so holding LMB keeps queueing swings.
	Input->BindAction(PrimaryAttackAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnPrimaryAttack);
	Input->BindAction(ElementalStrikeAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnElementalStrike);
}

bool AGrimVaultPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// While the console or the character window is open the Slate widget gets the keys; this only opens them.
	const bool bPressed = Params.Event == IE_Pressed;

	// The last device used decides how the hero aims, whether the cursor shows and which key prompts the GUI draws.
	if (Params.Key.IsGamepadKey())
	{
		// Analog keys report every frame; ignore stick drift.
		const bool bReal = Params.Key.IsAnalog() ? FMath::Abs(Params.AmountDepressed) > GamepadActivityThreshold : bPressed;
		if (bReal)
		{
			SetUsingGamepad(true);
		}
	}
	else if (Params.Key.IsMouseButton() || Params.Key == EKeys::MouseX || Params.Key == EKeys::MouseY)
	{
		SetUsingGamepad(false);
	}

	if (Params.Key == EKeys::Tilde && bPressed && Console && !IsCharacterWindowOpen())
	{
		Console->Toggle();
		return true;
	}
	if (bPressed && !IsCharacterWindowOpen() && !(Console && Console->IsOpen()))
	{
		if (Params.Key == EKeys::C || Params.Key == EKeys::Gamepad_Special_Right)
		{
			ToggleCharacterWindow(EGrimVaultCharacterTab::Sheet);
			return true;
		}
		if (Params.Key == EKeys::I)
		{
			ToggleCharacterWindow(EGrimVaultCharacterTab::Equipment);
			return true;
		}
	}

	const bool bHandled = Super::InputKey(Params);

	const bool bDodgeKey = Params.Key == EKeys::RightMouseButton
		|| Params.Key == EKeys::Gamepad_FaceButton_Right;
	if (bDodgeKey && (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick))
	{
		OnDodge();
		return true;
	}
	return bHandled;
}

void AGrimVaultPlayerController::SetUsingGamepad(bool bUsing)
{
	if (bUsingGamepad != bUsing)
	{
		bUsingGamepad = bUsing;
		bShowMouseCursor = !bUsing;
	}
}

void AGrimVaultPlayerController::ToggleEnemyAIDebug()
{
	UGrimVaultEnemyAIComponent::SetDebugDrawEnabled(!UGrimVaultEnemyAIComponent::IsDebugDrawEnabled());
}

void AGrimVaultPlayerController::DamageNearestEnemy(float Amount)
{
	UWorld* World = GetWorld();
	APawn* Hero = GetPawn();
	if (!World || !Hero)
	{
		return;
	}

	AGrimVaultEnemy* Nearest = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();
	const FVector HeroLoc = Hero->GetActorLocation();
	for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
	{
		if (It->IsDead())
		{
			continue;
		}
		const double DistSq = FVector::DistSquared2D(HeroLoc, It->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Nearest = *It;
		}
	}
	if (Nearest)
	{
		Nearest->ApplyDamage(Amount, Hero);
	}
}

void AGrimVaultPlayerController::KillNearestEnemy()
{
	DamageNearestEnemy(100000.0f);
}

void AGrimVaultPlayerController::KillAllEnemies()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<AGrimVaultEnemy> It(World); It; ++It)
	{
		if (!It->IsDead())
		{
			It->Die();
		}
	}
}

void AGrimVaultPlayerController::HeroSetHealth(float Value)
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->SetHealth(Value);
	}
}

void AGrimVaultPlayerController::HeroSetMana(float Value)
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->SetMana(Value);
	}
}

void AGrimVaultPlayerController::HeroSetDamage(float Value)
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->SetBaseDamage(Value);
	}
}

void AGrimVaultPlayerController::HeroSetMoveSpeedBonus(float PercentBonus)
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		const FName DebugGearSource(TEXT("DebugGear"));
		if (FMath::IsNearlyZero(PercentBonus))
		{
			Hero->RemoveMoveSpeedModifier(DebugGearSource);
		}
		else
		{
			Hero->SetMoveSpeedPercentBonus(DebugGearSource, PercentBonus);
		}
		UE_LOG(LogTemp, Log, TEXT("Hero move speed bonus set to %.1f%% -> %.1f uu/s (x%.2f)"),
			Hero->GetTotalMoveSpeedPercentBonus() * 100.0f,
			Hero->GetEffectiveWalkSpeed(),
			Hero->GetMoveSpeedMultiplier());
	}
}

void AGrimVaultPlayerController::HeroSetStat(const FString& Name, float Value)
{
	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn());
	if (!Hero)
	{
		return;
	}
	EGrimVaultStat Stat;
	if (Name.Equals(TEXT("STR"), ESearchCase::IgnoreCase)) { Stat = EGrimVaultStat::Strength; }
	else if (Name.Equals(TEXT("DEX"), ESearchCase::IgnoreCase)) { Stat = EGrimVaultStat::Dexterity; }
	else if (Name.Equals(TEXT("MAG"), ESearchCase::IgnoreCase)) { Stat = EGrimVaultStat::Magic; }
	else if (Name.Equals(TEXT("VIT"), ESearchCase::IgnoreCase)) { Stat = EGrimVaultStat::Vitality; }
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("HeroSetStat: unknown stat '%s' (use STR, DEX, MAG or VIT)"), *Name);
		return;
	}
	Hero->GetStats()->SetBaseAttribute(Stat, Value);
	HeroPrintStats();
}

void AGrimVaultPlayerController::HeroSetLevel(int32 Level)
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->GetStats()->SetLevel(Level);
		HeroPrintStats();
	}
}

void AGrimVaultPlayerController::HeroPrintStats()
{
	if (const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		const FString Text = Hero->GetStats()->DescribeStats(Hero->GetBaseDamage() + Hero->GetWeaponDamage());
		UE_LOG(LogTemp, Log, TEXT("Hero stats:\n%s"), *Text);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 8.0f, FColor::Yellow, Text);
		}
	}
}

void AGrimVaultPlayerController::OnPrimaryAttack()
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->Attack(Hero->FindAttackTarget());
	}
}

void AGrimVaultPlayerController::OnElementalStrike()
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		const FVector Target = Hero->CanAffordElementalStrike()
			? Hero->FindElementalStrikeTarget()
			: Hero->FindAttackTarget();
		Hero->ElementalStrike(Target);
	}
}

void AGrimVaultPlayerController::OnDodge()
{
	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn());
	if (!Hero)
	{
		return;
	}

	FVector Dir = Hero->GetMoveInputDirection();
	if (Dir.IsNearlyZero())
	{
		Dir = Hero->GetActorForwardVector().GetSafeNormal2D();
	}
	// A far point: a buffered (chained) roll re-aims from the hero's new position, so a near point could end up behind.
	Hero->Dodge(Hero->GetActorLocation() + Dir * 10000.0);
}
