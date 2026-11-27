// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPlayerController.h"

#include "DungeonLevelActor.h"
#include "DungeonPathfinder.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultFireGolem.h"
#include "GrimVaultGameModeBase.h"
#include "GrimVaultHUD.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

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
	GolemMoveAction = NewObject<UInputAction>(this);
	GolemMoveAction->ValueType = EInputActionValueType::Axis2D;

	InputContext = NewObject<UInputMappingContext>(this);
	InputContext->MapKey(ClickAction, EKeys::LeftMouseButton);
	InputContext->MapKey(AttackAction, EKeys::RightMouseButton);

	auto MapArrow = [this](FKey Key, bool bForwardAxis, bool bNegative)
	{
		FEnhancedActionKeyMapping& Mapping = InputContext->MapKey(GolemMoveAction, Key);
		if (bForwardAxis)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
		}
		if (bNegative)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(this));
		}
	};
	MapArrow(EKeys::Up, true, false);
	MapArrow(EKeys::Down, true, true);
	MapArrow(EKeys::Right, false, false);
	MapArrow(EKeys::Left, false, true);

	const FKey AnimKeys[] = { EKeys::Nine, EKeys::Eight, EKeys::Seven, EKeys::Six, EKeys::Five };
	const FKey AnimNumPadKeys[] = { EKeys::NumPadNine, EKeys::NumPadEight, EKeys::NumPadSeven, EKeys::NumPadSix, EKeys::NumPadFive };
	GolemAnimActions.Reset();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(AnimKeys); ++Index)
	{
		UInputAction* Action = NewObject<UInputAction>(this);
		Action->ValueType = EInputActionValueType::Boolean;
		GolemAnimActions.Add(Action);
		InputContext->MapKey(Action, AnimKeys[Index]);
		InputContext->MapKey(Action, AnimNumPadKeys[Index]);
	}

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(InputContext, 1);
	}

	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(InputComponent);
	Input->BindAction(ClickAction, ETriggerEvent::Started, this, &AGrimVaultPlayerController::OnClickStarted);
	Input->BindAction(ClickAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnClickHeld);
	// Triggered fires every frame while held, so holding the button keeps queueing swings at the cursor.
	Input->BindAction(AttackAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnAttack);
	Input->BindAction(GolemMoveAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnGolemMove);
	for (int32 Index = 0; Index < GolemAnimActions.Num(); ++Index)
	{
		Input->BindAction(GolemAnimActions[Index], ETriggerEvent::Started, this, &AGrimVaultPlayerController::OnGolemAnim, Index);
	}
}

void AGrimVaultPlayerController::OnGolemMove(const FInputActionValue& Value)
{
	const AGrimVaultGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AGrimVaultGameModeBase>() : nullptr;
	if (AGrimVaultFireGolem* Golem = GameMode ? GameMode->GetFireGolem() : nullptr)
	{
		Golem->MoveByInput(Value.Get<FVector2D>());
	}
}

void AGrimVaultPlayerController::OnGolemAnim(int32 Index)
{
	const AGrimVaultGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AGrimVaultGameModeBase>() : nullptr;
	if (AGrimVaultFireGolem* Golem = GameMode ? GameMode->GetFireGolem() : nullptr)
	{
		Golem->TriggerAnimation(Index);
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

bool AGrimVaultPlayerController::IsCursorOverHUD() const
{
	const AGrimVaultHUD* GrimHUD = Cast<AGrimVaultHUD>(GetHUD());
	double MouseX = 0.0;
	double MouseY = 0.0;
	return GrimHUD && GetMousePosition(MouseX, MouseY) && GrimHUD->IsPointOverHUD(FVector2D(MouseX, MouseY));
}

void AGrimVaultPlayerController::OnAttack()
{
	if (IsCursorOverHUD())
	{
		return;
	}
	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn());
	FHitResult Hit;
	if (Hero && GetHitResultUnderCursor(ECC_Visibility, false, Hit))
	{
		Hero->Attack(Hit.ImpactPoint);
	}
}

void AGrimVaultPlayerController::OnClickStarted()
{
	if (IsCursorOverHUD())
	{
		return;
	}
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->ClearQueuedAttack();
	}
	MoveToCursor();
}

void AGrimVaultPlayerController::OnClickHeld()
{
	if (IsCursorOverHUD())
	{
		return;
	}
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
