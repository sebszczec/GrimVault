// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPlayerController.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultEnemyAIComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"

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
}

void AGrimVaultPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	PrimaryAttackAction = NewObject<UInputAction>(this);
	PrimaryAttackAction->ValueType = EInputActionValueType::Boolean;

	InputContext = NewObject<UInputMappingContext>(this);
	InputContext->MapKey(PrimaryAttackAction, EKeys::LeftMouseButton);

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(InputContext, 1);
	}

	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(InputComponent);
	// Triggered fires every frame while held, so holding LMB keeps queueing swings.
	Input->BindAction(PrimaryAttackAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnPrimaryAttack);
}

bool AGrimVaultPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	const bool bHandled = Super::InputKey(Params);
	if (Params.Key == EKeys::RightMouseButton && (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick))
	{
		OnDodge();
		return true;
	}
	return bHandled;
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
		UE_LOG(LogTemp, Log, TEXT("Hero move speed bonus set to %.1f%% -> Walk: %.1f uu/s, Run: %.1f uu/s (x%.2f)"),
			Hero->GetTotalMoveSpeedPercentBonus() * 100.0f,
			Hero->GetEffectiveWalkSpeed(),
			Hero->GetEffectiveRunSpeed(),
			Hero->GetMoveSpeedMultiplier());
	}
}

void AGrimVaultPlayerController::OnPrimaryAttack()
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->Attack(Hero->FindAttackTarget());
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
