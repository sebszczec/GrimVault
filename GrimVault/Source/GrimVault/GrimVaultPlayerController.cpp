// Fill out your copyright notice in the Description page of Project Settings.

#include "GrimVaultPlayerController.h"

#include "DungeonLevelActor.h"
#include "DungeonPathfinder.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultEnemy.h"
#include "GrimVaultEnemyAIComponent.h"
#include "GrimVaultGameModeBase.h"
#include "GrimVaultHUD.h"
#include "InputAction.h"
#include "InputActionValue.h"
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
	Skill1Action = NewObject<UInputAction>(this);
	Skill1Action->ValueType = EInputActionValueType::Boolean;
	DodgeAction = NewObject<UInputAction>(this);
	DodgeAction->ValueType = EInputActionValueType::Boolean;

	InputContext = NewObject<UInputMappingContext>(this);
	InputContext->MapKey(ClickAction, EKeys::LeftMouseButton);
	InputContext->MapKey(Skill1Action, EKeys::One);
	InputContext->MapKey(Skill1Action, EKeys::NumPadOne);
	InputContext->MapKey(DodgeAction, EKeys::RightMouseButton);

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(InputContext, 1);
	}

	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(InputComponent);
	Input->BindAction(ClickAction, ETriggerEvent::Started, this, &AGrimVaultPlayerController::OnClickStarted);
	Input->BindAction(ClickAction, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnClickHeld);
	// Triggered fires every frame while held, so holding key 1 keeps queueing swings at the cursor.
	Input->BindAction(Skill1Action, ETriggerEvent::Triggered, this, &AGrimVaultPlayerController::OnSkill1);
	Input->BindAction(DodgeAction, ETriggerEvent::Started, this, &AGrimVaultPlayerController::OnDodge);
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

bool AGrimVaultPlayerController::IsCursorOverHUD() const
{
	const AGrimVaultHUD* GrimHUD = Cast<AGrimVaultHUD>(GetHUD());
	double MouseX = 0.0;
	double MouseY = 0.0;
	return GrimHUD && GetMousePosition(MouseX, MouseY) && GrimHUD->IsPointOverHUD(FVector2D(MouseX, MouseY));
}

void AGrimVaultPlayerController::OnSkill1()
{
	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn());
	if (!Hero)
	{
		return;
	}

	FVector Target = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 200.0f;
	FHitResult Hit;
	if (!IsCursorOverHUD() && GetHitResultUnderCursor(ECC_Visibility, false, Hit))
	{
		Target = Hit.ImpactPoint;
	}
	Hero->Attack(Target);
}

void AGrimVaultPlayerController::OnDodge()
{
	if (IsCursorOverHUD())
	{
		return;
	}
	AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn());
	if (!Hero)
	{
		return;
	}

	FVector Target = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 200.0f;
	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_Visibility, false, Hit))
	{
		Target = Hit.ImpactPoint;
	}
	Hero->Dodge(Target);
}

void AGrimVaultPlayerController::OnClickStarted()
{
	const AGrimVaultHUD* GrimHUD = Cast<AGrimVaultHUD>(GetHUD());
	double MouseX = 0.0;
	double MouseY = 0.0;
	if (GrimHUD && GetMousePosition(MouseX, MouseY))
	{
		const FVector2D MousePos(MouseX, MouseY);
		if (GrimHUD->GetSkillSlotAtPoint(MousePos) == 0)
		{
			if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
			{
				Hero->Attack(Hero->GetActorLocation() + Hero->GetActorForwardVector() * 200.0f);
			}
			return;
		}
		if (GrimHUD->IsPointOverHUD(MousePos))
		{
			return;
		}
	}
	if (AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(GetPawn()))
	{
		Hero->ClearQueuedAttack();
		Hero->ClearQueuedDodge();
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
	// The hero stands still while swinging or rolling; a path clicked meanwhile is walked afterwards.
	if (const AGrimVaultCharacter* Hero = Cast<AGrimVaultCharacter>(ControlledPawn); Hero && (Hero->IsAttacking() || Hero->IsDodging()))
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
