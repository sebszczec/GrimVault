// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPlayerController.h"

#include "DungeonLevelActor.h"
#include "DungeonPathfinder.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultGameModeBase.h"
#include "InputAction.h"
#include "InputMappingContext.h"

namespace
{
	/** How often the path is recomputed while the button is held, in seconds. */
	constexpr double RepathInterval = 0.15;
	/** Distance at which a waypoint counts as reached. */
	constexpr double ArriveDistance = 40.0;
	/** Hits below this height are on the floor; higher ones are on walls or props. */
	constexpr double FloorHitHeight = 50.0;
}

AGrimVaultPlayerController::AGrimVaultPlayerController()
{
	bShowMouseCursor = true;
	DefaultMouseCursor = EMouseCursor::Crosshairs;
}

void AGrimVaultPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
}

void AGrimVaultPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	ClickAction = NewObject<UInputAction>(this);
	ClickAction->ValueType = EInputActionValueType::Boolean;
	AttackAction = NewObject<UInputAction>(this);
	AttackAction->ValueType = EInputActionValueType::Boolean;
	InputContext = NewObject<UInputMappingContext>(this);
	InputContext->MapKey(ClickAction, EKeys::LeftMouseButton);
	InputContext->MapKey(AttackAction, EKeys::RightMouseButton);

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(InputContext, 1);
	}

	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(InputComponent);
	Input->BindAction(ClickAction, ETriggerEvent::Started, this, &AGrimVaultPlayerController::OnClickStarted);
	Input->BindAction(ClickAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnClickHeld);
	// Triggered fires every frame while held, so holding the button keeps queueing swings at the cursor.
	Input->BindAction(AttackAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnAttack);
}

void AGrimVaultPlayerController::OnAttack()
{
	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn());
	FHitResult Hit;
	if (Hero && GetHitResultUnderCursor(ECC_Visibility, false, Hit))
	{
		Hero->Attack(Hit.ImpactPoint);
	}
}

void AGrimVaultPlayerController::OnClickStarted()
{
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->ClearQueuedAttack();
	}
	MoveToCursor();
}

void AGrimVaultPlayerController::OnClickHeld()
{
	if (GetWorld()->GetTimeSeconds() - LastPathTime >= RepathInterval)
	{
		MoveToCursor();
	}
}

void AGrimVaultPlayerController::MoveToCursor()
{
	LastPathTime = GetWorld()->GetTimeSeconds();
	const AGrimVaultGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AGrimVaultGameModeBase>();
	const ADungeonLevelActor* Dungeon = GameMode ? GameMode->GetDungeon() : nullptr;
	APawn* ControlledPawn = GetPawn();
	FHitResult Hit;
	if (!Dungeon || !ControlledPawn || !GetHitResultUnderCursor(ECC_Visibility, false, Hit))
	{
		return;
	}

	TArray<FVector> NewPath;
	const bool bOnFloor = Hit.ImpactPoint.Z < FloorHitHeight;
	if (DungeonPathfinder::FindPath(*Dungeon, ControlledPawn->GetActorLocation(), Hit.ImpactPoint, bOnFloor, NewPath))
	{
		Path = MoveTemp(NewPath);
		PathIndex = 0;
	}
}

void AGrimVaultPlayerController::CancelPath()
{
	Path.Reset();
	PathIndex = 0;
}

void AGrimVaultPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || !Path.IsValidIndex(PathIndex))
	{
		return;
	}
	// The hero stands still while swinging; a path clicked meanwhile is walked afterwards.
	if (const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(ControlledPawn); Hero && Hero->IsAttacking())
	{
		return;
	}
	const FVector Location = ControlledPawn->GetActorLocation();
	FVector ToTarget = Path[PathIndex] - Location;
	ToTarget.Z = 0.0;
	if (ToTarget.Size() < ArriveDistance)
	{
		if (++PathIndex >= Path.Num())
		{
			CancelPath();
		}
		return;
	}
	ControlledPawn->AddMovementInput(ToTarget.GetSafeNormal());
}
